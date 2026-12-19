/* The multiflex firmware's FlexRadio client on the PC, against
 * tools/mock_flex.py -- the knob's own code (flex_client, flex_parse,
 * vfo_tune, ptt_fsm), ESP-IDF stood in for by stubs.c. One scenario a run,
 * as radio_start() runs once in a firmware's life; run.sh starts a mock for
 * each, and gives its log, where the mock says what the knob sent and where
 * the slice would transmit after it:
 *
 *   flexhost basic     <port> <log>   the antennas, both ways; memory mode,
 *                                     stepping, a repeater's shift and tone
 *                                     -- the transmit offset set after each
 *                                     memory apply, as the radio leaves it
 *                                     stale -- and back to the VFO, simplex
 *   flexhost refuse    <port> <log>   (--refuse-apply) memory apply refused:
 *                                     the slice tuned by hand, shift and tone
 *   flexhost airrefuse <port> <log>   (--refuse-apply --air-on-apply) refused
 *                                     with another station on the air: tuned
 *                                     only once it is back on receive
 *   flexhost change    <port> <log>   (--change-after 6) a memory renamed,
 *                                     one added, the one shown removed
 *   flexhost other     <port> <log>   another station tunes the slice away
 *
 * The MIC profile the page keeps for the knob's station (GitHub #31): a
 * name, kept (kvstore, and /api/flexprofile) -- and nothing about it said to
 * the radio, ever: no `profile`, no `info`, no `transmit set` (VOX, DAX,
 * inhibit), no `mic` command, whatever the radio, the session or the page
 * does. Every scenario checks that, these each in their own way:
 *
 *   flexhost micpref   <port> <log>  a name kept from before the start; the
 *                                    page changes it, again and again, has
 *                                    bad names, a transmit or a global one,
 *                                    two at once, refused, sets the radio's
 *                                    default, and one a card does not take --
 *                                    each kept or not, as said, and nothing
 *                                    sent for any of it
 *   flexhost micdrop   <port> <log>  (--drop-after 6) a new session: nothing
 *   flexhost micbound  <port> <log>  (--station) the dial for another
 *                                    station: nothing, and the page's name
 *                                    kept as it was
 *   flexhost micair    <port> <log>  (--air-on-connect 3) another station on
 *                                    the air: nothing
 *   flexhost micold    <port> <log>  (--fw-version 3.4.24.0) a SmartSDR that
 *                                    keeps one MIC profile for every station:
 *                                    nothing, not even its version asked
 *   flexhost micnover  <port> <log>  (--fw-version silent) one that would not
 *                                    say: the same
 *   flexhost micstatus <port> <log>  (--profile-status) the radio says its MIC
 *                                    profiles unasked: nothing done with it
 *   flexhost micbadkept <port> <log> a name no profile can have, kept by hand:
 *                                    left out, the radio's default shown
 *
 * The radio's own bands beyond HF and 6 m (GitHub #52): a FLEX-6700's 2 m
 * and the transverters SmartSDR has -- chosen, dialled, refused, read back
 * to the Hz into GHz -- and nothing but `slice tune` sent for any of it: no
 * key, no transverter's setup, no band button, no antenna, no power. The
 * model is the one the mock announces (--announce), heard as the knob hears
 * it. Synthetic, all of it: the transverters' edges are the mock's own.
 *
 *   flexhost xvtr6700 <port> <log>   a FLEX-6700 with two transverters and
 *                                    one not valid: its 2 m and theirs offered,
 *                                    each tuned, dialled to its edge, refused
 *                                    past it, in a gap, past the face; 10368.1
 *                                    MHz to the Hz; no key there; HF as ever
 *   flexhost xvtr6600 <port> <log>   a FLEX-6600, none: nothing offered, 2 m
 *                                    refused and the dial back where it was
 *   flexhost xvtrlive <port> <log>   one added, one removed, one made not
 *                                    valid, on the air: the list follows,
 *                                    the slice stays where the radio has it
 *   flexhost xvtrjunk <port> <log>   statuses malformed, partial, too many,
 *                                    too long, two on one frequency
 *   flexhost xvtrdrop <port> <log>   a new session after a drop: one deleted
 *                                    meanwhile, another model at the address
 *   flexhost xvtrbound <port> <log>  the dial for another station: its slice
 *                                    tuned to a transverter, no other made
 *   flexhost xvtrother <port> <log>  another station puts the slice on 23 cm:
 *                                    the dial goes on from there, not to 54 MHz
 *
 * Each check prints PASS or FAIL; the exit status counts the failures. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include "esp_http_server.h"
#include "flex_bands.h"
#include "kvstore.h"
#include "ptt_fsm.h"
#include "radio.h"

size_t radio_web_endpoints(const httpd_uri_t **out);
bool fh_logged(const char *needle);
int  fh_log_count(const char *needle);
static int s_fails;

static void check(bool ok, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char what[300];
    vsnprintf(what, sizeof what, fmt, ap);
    va_end(ap);
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    fflush(stdout);
    if (!ok) s_fails++;
}

/* The mock's log (run.sh writes it): what the knob sent, and where the slice
 * would transmit after it. */
static char s_mocklog[256];
static char *mock_text(void)
{
    static char buf[1 << 20];
    FILE *f = fopen(s_mocklog, "r");
    if (!f) { buf[0] = 0; return buf; }
    const size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}
/* The last "transmits on X MHz": X, or "" for none. */
static const char *last_tx(void)
{
    static char out[24];
    out[0] = 0;
    const char *t = mock_text(), *p, *last = NULL;
    for (p = t; (p = strstr(p, "transmits on ")); p++) last = p;
    if (last) sscanf(last + 13, "%23s", out);
    return out;
}
static bool mock_has(const char *needle) { return strstr(mock_text(), needle) != NULL; }
static int mock_count(const char *needle)
{
    int k = 0;
    for (const char *p = mock_text(); (p = strstr(p, needle)); p++) k++;
    return k;
}
/* Where a needle first is in the mock's log: its offset, or -1 -- or the
 * first from an offset on. */
static long mock_at(const char *needle)
{
    const char *t = mock_text(), *p = strstr(t, needle);
    return p ? (long)(p - t) : -1;
}
static long mock_at_from(long from, const char *needle)
{
    const char *t = mock_text();
    if (from < 0 || from > (long)strlen(t)) return -1;
    const char *p = strstr(t + from, needle);
    return p ? (long)(p - t) : -1;
}

static radio_status_t s;
static radio_status_t *st(void) { radio_get_status(&s); return &s; }
static void ms(int n) { usleep((useconds_t)n * 1000); }

/* ---- the radio's own bands (GitHub #52) ---- */
static flex_band_t s_b[FLEX_BANDS_MAX];
static int s_nb;
static int bands(void) { return s_nb = flex_bands(s_b, FLEX_BANDS_MAX); }
static bool band_is(int i, const char *name, long long hz, bool own)
{
    return i < s_nb && !strcmp(s_b[i].name, name) && (long long)s_b[i].hz == hz && s_b[i].own == own;
}
static void bands_dump(const char *when)
{
    bands();
    printf("  [%s] %d band(s):", when, s_nb);
    for (int i = 0; i < s_nb; i++)
        printf(" %s@%lld%s%s", s_b[i].name, (long long)s_b[i].hz, s_b[i].own ? "(own)" : "",
               s_b[i].shared ? "(shared)" : "");
    printf("\n");
    fflush(stdout);
}
static bool wait_bands(int n, int ms_max)
{
    for (int t = 0; t < ms_max; t += 50) { if (bands() == n) return true; ms(50); }
    return false;
}
static const char *band_now(void)
{
    static char n[FLEX_BAND_NAME];
    flex_band_now(n, sizeof n);
    return n;
}
static bool wait_band_now(const char *name, int ms_max)
{
    for (int t = 0; t < ms_max; t += 50) { if (!strcmp(band_now(), name)) return true; ms(50); }
    return false;
}
static bool wait_f(long long hz, int ms_max)
{
    for (int t = 0; t < ms_max; t += 20) { if ((long long)st()->f_display == hz) return true; ms(20); }
    return false;
}
/* Asked for, as the band chooser asks: there, and the radio's answer in. */
static void go(long long hz) { radio_goto_freq(hz); ms(400); }
/* The dial turned, one detent at a time, as a hand turns it. */
static void turn(int detents, int32_t step)
{
    for (int i = 0; i < (detents < 0 ? -detents : detents); i++) {
        radio_tune_by(detents < 0 ? -1 : 1, 1, step);
        ms(80);
    }
    ms(400);
}
/* The mock's log as it is now: where the knob's next commands will be. */
static long mock_len(void) { return (long)strlen(mock_text()); }
/* Every command the knob sent from `from` on is `slice tune <slice> <MHz>`:
 * how many, or -1 at the first that is not (printed). */
static int only_tunes(long from, int slice)
{
    const char *t = mock_text();
    if (from > (long)strlen(t)) return -1;
    char want[32];
    snprintf(want, sizeof want, "slice tune %d ", slice);
    int k = 0;
    for (const char *p = t + from; (p = strstr(p, "<- C")); p++) {
        const char *c = strchr(p, '|');
        if (!c) break;
        c++;
        if (strncmp(c, want, strlen(want)) != 0) {
            const char *e = strchr(c, '\n');
            printf("  not a tune: %.*s\n", (int)(e ? e - c : 60), c);
            return -1;
        }
        k++;
    }
    return k;
}
/* Nothing of a transmitter, a transverter's setup or a band button, ever. */
static void never_keyed(void)
{
    check(!mock_has("|xmit") && !mock_has("|transmit") && !mock_has("|atu"),
          "never keyed, never a tune carrier or a tuner: %d %d %d",
          mock_count("|xmit"), mock_count("|transmit"), mock_count("|atu"));
    check(mock_count("|xvtr ") == 0 && !mock_has("band="),
          "never a transverter's setup or a band button (%d)", mock_count("|xvtr "));
    check(!mock_has("|slice set 0 rxant") && !mock_has("|slice set 0 txant"), "never an antenna");
    check(!mock_has("|slice set") || mock_count("|slice set") == mock_count("|slice set 0 tx=1") +
              mock_count("|slice set 0 active=1"), "never a slice's setting: %d", mock_count("|slice set"));
    check(!mock_has("!!!"), "the mock saw nothing amiss");
}
static bool xvtr_scenario(const char *sc) { return strncmp(sc, "xvtr", 4) == 0; }

static bool wait_log(const char *needle, int ms_max)
{
    for (int t = 0; t < ms_max; t += 20) { if (fh_logged(needle)) return true; ms(20); }
    return false;
}
static bool wait_mock(const char *needle, int ms_max)
{
    for (int t = 0; t < ms_max; t += 50) { if (mock_has(needle)) return true; ms(50); }
    return false;
}

/* The configuration page's request to the knob's own handler, as webcfg
 * passes it on (behind the page's login, which is webcfg's): its status
 * (200 for none set), and its answer in out. */
static int web(const char *method, const char *uri, const char *body, char *out, size_t cap)
{
    const httpd_uri_t *u;
    const size_t n = radio_web_endpoints(&u);
    const httpd_method_t m = strcmp(method, "POST") == 0 ? HTTP_POST : HTTP_GET;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(u[i].uri, uri) != 0 || u[i].method != m) continue;
        static httpd_req_t r;
        memset(&r, 0, sizeof r);
        r.content_len = body ? strlen(body) : 0;
        r.fh_body = body;
        r.user_ctx = u[i].user_ctx;
        u[i].handler(&r);
        snprintf(out, cap, "%s", r.fh_out);
        return r.fh_status[0] ? atoi(r.fh_status) : 200;
    }
    snprintf(out, cap, "no %s %s", method, uri);
    return 404;
}
static char s_page[8192];
static const char *mic_page(void)
{
    web("GET", "/api/flexprofile", NULL, s_page, sizeof s_page);
    return s_page;
}
static bool page_has(const char *needle) { return strstr(mic_page(), needle) != NULL; }

/* A name kept as the page keeps it (kvstore, "flex"), before the start. */
static void keep(const char *key, const char *v)
{
    kv_handle_t h;
    if (kv_open("flex", &h) == ESP_OK) kv_set_str(h, key, v);
}
static bool kept(const char *key, char *v, size_t cap)
{
    kv_handle_t h;
    size_t n = cap;
    return kv_open("flex", &h) == ESP_OK && kv_get_str(h, key, v, &n) == ESP_OK;
}
static bool mic_scenario(const char *sc) { return strncmp(sc, "mic", 3) == 0; }

/* What the knob must never send about its MIC profile -- or about what the
 * radio transmits with: a count of each in the mock's log. */
static int said_about_profiles(void)
{
    return mock_count("|profile") + mock_count("|info") + mock_count("|transmit set") + mock_count("|mic ");
}
/* What else changes the radio: each a count, to see a page's save add none. */
static int radio_changes(void)
{
    return mock_count("|slice ") + mock_count("|transmit") + mock_count("|xmit") + mock_count("|client ") +
           mock_count("|memory ") + mock_count("|atu") + mock_count("|filt ") + mock_count("|display ") +
           mock_count("|stream ") + mock_count("|sub ") + said_about_profiles();
}

static void dump(const char *when)
{
    st();
    printf("  [%s] link=%d f=%lld mode=%s has_mem=%d mem_all=%d mem_state=%u mem_ch=%u name='%s' dup=%d off=%ld tone=%u "
           "n_ant=%u ant=%u have_ant=%d names='%s' n_tx=%u tx=%u have_tx=%d tx_names='%s'\n",
           when, s.link, (long long)s.f_display, s.mode, s.has_memories, s.mem_all, s.mem_state,
           (unsigned)s.mem_ch, s.mem_name, s.mem_duplex, (long)s.mem_offset_hz, (unsigned)s.mem_tone_dhz,
           s.n_ant, s.ant, s.have_ant, s.ant_names, s.n_tx_ant, s.tx_ant, s.have_tx_ant, s.tx_ant_names);
    fflush(stdout);
}

/* A second station on the mock, changing the slice as another client would. */
static void other_station(int port, const char *cmd)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
    inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) { perror("connect"); return; }
    char line[256];
    snprintf(line, sizeof line, "C1|%s\n", cmd);
    ms(200);
    if (write(fd, line, strlen(line)) < 0) perror("write");
    ms(300);
    close(fd);
}

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    const char *sc = argv[1];
    const int port = atoi(argv[2]);
    snprintf(s_mocklog, sizeof s_mocklog, "%s", argc > 3 ? argv[3] : "logs/mock.log");
    /* The MIC profile's scenarios start with one kept, as a page set it --
     * or, for micbadkept, one no profile can have, as a card written by hand. */
    if (!strcmp(sc, "micbadkept")) keep("micprof", "Kn*ob");
    else if (mic_scenario(sc)) keep("micprof", "VFO-Knob");
    radio_start("127.0.0.1", (uint16_t)port, "", "");
    int t = 0;
    if (!strcmp(sc, "micbound") || !strcmp(sc, "xvtrbound")) {
        /* Asked: our own station, or the dial for thinkstation -- the dial. */
        while (!st()->n_choices && t < 5000) { ms(50); t += 50; }
        check(s.n_choices == 2, "asked: own, or the dial for the station (%u choices)", s.n_choices);
        radio_choose(1);
    }
    while (st()->link != RADIO_LINK_READY && t < 8000) { ms(50); t += 50; }
    check(s.link == RADIO_LINK_READY, "link READY (%d ms)", t);
    ms(800);
    dump("ready");
    check(s.has_memories, "has_memories");
    check(s.mem_all, "mem_all");
    check(s.n_ant == 6 && !strcmp(s.ant_names, "ANT1,ANT2,RX_A,RX_B,XVTA,XVTB"), "receive antennas listed: %u '%s'", s.n_ant, s.ant_names);
    check(s.n_tx_ant == 4 && !strcmp(s.tx_ant_names, "ANT1,ANT2,XVTA,XVTB"), "transmit antennas listed: %u '%s'", s.n_tx_ant, s.tx_ant_names);
    check(s.have_ant && s.ant == 0 && s.have_tx_ant && s.tx_ant == 0, "ANT1 both ways");
    if (!mic_scenario(sc)) {
        /* None kept: the radio's default, and not a word of profiles. */
        check(page_has("\"ok\":true") && page_has("\"mic\":\"\"") && !page_has("\"tx\""),
              "the page: the radio's default, the MIC profile alone (%s)", s_page);
        check(!fh_logged("profile"), "...and none in the log");
    }

    if (!strcmp(sc, "basic")) {
        radio_set_antenna(2, false);
        ms(300);
        dump("rxant");
        check(fh_logged("receive antenna: RX_A"), "rxant=RX_A sent");
        check(st()->ant == 2, "status shows RX_A (ant=2)");
        radio_set_tx_antenna(1);
        ms(300);
        check(fh_logged("transmit antenna: ANT2"), "txant=ANT2 sent");
        check(st()->tx_ant == 1, "status shows TX ANT2");
        radio_set_antenna(9, false);           /* past the list */
        ms(200);
        check(st()->ant == 2, "an antenna past the list changes nothing");

        radio_memory_mode(true);
        ms(500);
        dump("memory mode");
        check(st()->mem_state == RADIO_MEM_READY, "memory mode READY");
        check(fh_logged("memory mode: M"), "memory mode logged");
        const unsigned first = s.mem_ch;
        const long long f0 = (long long)s.f_display;
        /* one detent: the next memory up in frequency */
        radio_tune_by(1, 1, 100);
        ms(400);
        dump("+1");
        check(s.mem_ch != first && (long long)s.f_display > f0, "one detent: the next memory up (M%u %lld -> M%u %lld)", first, f0, (unsigned)s.mem_ch, (long long)s.f_display);
        /* five quick detents */
        for (int i = 0; i < 5; i++) { radio_tune_by(1, 1, 100); ms(10); }
        ms(500);
        dump("+5");
        radio_tune_by(-1, 1, 100);
        ms(400);
        dump("-1");
        /* the memory with a shift: find it by stepping */
        for (int i = 0; i < 6 && st()->mem_duplex == 0; i++) { radio_tune_by(1, 1, 100); ms(300); }
        dump("shifted");
        check(s.mem_duplex == -1 && s.mem_offset_hz == 100000 && s.mem_tone_dhz == 797 && !strcmp(s.mem_name, "ON0TEN"),
              "ON0TEN shows DUP- 100 kHz T79.7");
        ms(300);
        check(!strcmp(last_tx(), "29.520000"), "ON0TEN applied: the slice transmits 100 kHz down, on 29.520 (mock: %s)", last_tx());
        check(mock_has("tx_offset_freq=-0.100000 fm_tone_mode=ctcss_tx fm_tone_value=79.7"),
              "...its TX offset and tone set after memory apply");
        /* the next memory up, a simplex one: no shift left behind */
        radio_tune_by(1, 1, 100);
        ms(400);
        dump("after ON0TEN");
        check(st()->mem_duplex == 0 && !strcmp(last_tx(), "50.150000"),
              "the next memory, simplex: transmits on its own frequency (mock: %s)", last_tx());
        /* up the list: 145.000 shifted up 600 kHz, then 70 cm 7.6 MHz down */
        radio_tune_by(1, 1, 100);
        ms(400);
        dump("up");
        check(st()->mem_duplex == 1 && !strcmp(last_tx(), "145.600000"),
              "a memory shifted up: transmits 600 kHz up (mock: %s)", last_tx());
        radio_tune_by(1, 1, 100);
        ms(400);
        dump("70 cm");
        check(st()->mem_duplex == -1 && st()->mem_offset_hz == 7600000 && !strcmp(last_tx(), "431.550000"),
              "70 cm, 7.6 MHz down: transmits on 431.550 (mock: %s)", last_tx());
        check(mock_has("fm_repeater_offset_freq=7.600000 tx_offset_freq=-7.600000 fm_tone_mode=ctcss_tx fm_tone_value=74.4"),
              "...its offset and tone, in the radio's words");
        radio_tune_by(-3, 1, 100);
        ms(500);
        check(!strcmp(last_tx(), "29.520000"), "back on ON0TEN: 29.520 again (mock: %s)", last_tx());
        radio_memory_mode(false);
        ms(400);
        dump("vfo");
        check(st()->mem_state == RADIO_MEM_OFF, "back to VFO");
        check(fh_logged("VFO mode, simplex"), "VFO mode, simplex logged");
        check(!strcmp(last_tx(), "29.620000"), "VFO: simplex, transmits on the receive frequency (mock: %s)", last_tx());
        check(mock_has("repeater_offset_dir=simplex tx_offset_freq=0.000000"), "...simplex sent in lower case, with the offset zeroed");
        check(!mock_has("!!!"), "the mock saw nothing amiss");
        /* tuning in VFO mode works */
        const long long fv = (long long)st()->f_display;
        radio_tune_by(10, 1, 100);
        ms(400);
        check((long long)st()->f_display == fv + 1000, "VFO tunes again: %lld -> %lld", fv, (long long)st()->f_display);
        /* goto_freq in memory mode leaves it */
        radio_memory_mode(true);
        ms(400);
        radio_goto_freq(7100000);
        ms(500);
        dump("goto");
        check(st()->mem_state == RADIO_MEM_OFF, "a frequency asked for leaves memory mode");
    } else if (!strcmp(sc, "refuse")) {
        radio_memory_mode(true);
        ms(800);
        dump("refused");
        check(wait_log("tuned there by hand", 1500), "refused apply: tuned by hand");
        ms(300);
        /* (The command after the tune: not its number, which a command
         * more at the start -- `sub xvtr all` -- moves on.) */
        const long tuned = mock_at("slice tune 0 14.074000");
        check(tuned >= 0 && mock_at_from(tuned, "|slice set 0 repeater_offset_dir=simplex") > tuned,
              "...tuned, then its shift and tone set");
        /* The refused memory with a shift: tuned by hand, shift and tone too. */
        for (int i = 0; i < 6 && st()->mem_duplex == 0; i++) { radio_tune_by(1, 1, 100); ms(400); }
        ms(400);
        dump("by hand, shifted");
        check(!strcmp(last_tx(), "29.520000"), "a repeater memory tuned by hand transmits 100 kHz down (mock: %s)", last_tx());
    } else if (!strcmp(sc, "airrefuse")) {
        /* (mock --refuse-apply --air-on-apply) The refusal comes with
         * another station on the air: nothing tuned until it is off. */
        radio_memory_mode(true);
        check(wait_log("radio transmitting (another station)", 1500), "another station on the air");
        ms(300);
        check(!fh_logged("tuned there by hand"), "refused on the air: not tuned by hand yet");
        check(wait_log("tuned there by hand", 3000), "...tuned by hand once it is back on receive");
        ms(300);
        const long back = mock_at("another station back on receive"), tune = mock_at("|slice tune 0");
        check(back >= 0 && tune > back, "the slice tuned only after the other station's over (%ld, %ld)", back, tune);
    } else if (!strcmp(sc, "change")) {
        radio_memory_mode(true);
        ms(400);
        dump("before");
        ms(7000);
        dump("after changes");
        check(fh_logged("memory 4, the one shown, was removed") || st()->mem_state == RADIO_MEM_READY, "still sane after rename/add/remove");
    } else if (!strcmp(sc, "micpref")) {
        char out[8192], v[64];
        check(page_has("\"ok\":true") && page_has("\"mic\":\"VFO-Knob\"") && !page_has("\"tx\""),
              "the page: the name kept from before, the MIC profile alone (%s)", s_page);
        ms(2500);
        check(said_about_profiles() == 0, "a name kept: nothing said about it to the radio");
        const int before = radio_changes();
        /* Another name, and the same again and again, as a user retries. */
        int code = web("POST", "/api/flexprofile", "mic=Default+FHM-1", out, sizeof out);
        check(code == 200 && strstr(out, "\"ok\":true") && strstr(out, "\"mic\":\"Default FHM-1\"") &&
              !strstr(out, "\"tx\""), "the page sets Default FHM-1: %d %s", code, out);
        check(kept("micprof", v, sizeof v) && !strcmp(v, "Default FHM-1"), "...kept: '%s'", v);
        int again = 0;
        for (int i = 0; i < 5; i++)
            again += web("POST", "/api/flexprofile", "mic=Default+FHM-1", out, sizeof out) == 200;
        check(again == 5, "the same, five times over: %d taken", again);
        check(page_has("\"mic\":\"Default FHM-1\""), "the page: Default FHM-1 (%s)", s_page);
        /* Nothing the knob keeps: refused, as it was, nothing sent. */
        static const char *const BAD[] = {
            "mic=Kn%22ob", "mic=%G1", "mic=Knob*", "mic=a%5Eb", "mic=+Knob", "mic=Knob+", "mic=a%7Cb", "mic=a%3Db",
            "mic=Caf%C3%A9", "mic=a%00b", "mic=12345678901234567890123456789012345678901",          /* 41 */
            "tx=VFO-Knob", "global=Contest", "mic=VFO-Knob&tx=VFO-Knob", "tx=VFO-Knob&mic=VFO-Knob",
            "mic=A&mic=B", "mic=A&", "mic", "nothing=1", "",
        };
        int refused = 0;
        for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
            code = web("POST", "/api/flexprofile", BAD[i], out, sizeof out);
            const bool r = code == 400 && strstr(out, "\"ok\":false") && strstr(out, "\"mic\":\"Default FHM-1\"");
            if (!r) check(false, "refused '%s': %d %s", BAD[i], code, out);
            refused += r;
        }
        check(refused == (int)(sizeof BAD / sizeof BAD[0]), "refused, each, the name as it was: %d of %d",
              refused, (int)(sizeof BAD / sizeof BAD[0]));
        char big[400];
        memset(big, 'x', sizeof big - 1);
        big[sizeof big - 1] = 0;
        memcpy(big, "mic=", 4);
        code = web("POST", "/api/flexprofile", big, out, sizeof out);
        check(code == 400 && strstr(out, "\"ok\":false"), "a body too long refused: %d", code);
        check(kept("micprof", v, sizeof v) && !strcmp(v, "Default FHM-1") && !kept("txprof", v, sizeof v),
              "...nothing else kept, no transmit profile");
        /* The radio's default: the name forgotten. */
        code = web("POST", "/api/flexprofile", "mic=", out, sizeof out);
        check(code == 200 && strstr(out, "\"ok\":true") && strstr(out, "\"mic\":\"\""), "the radio's default: %d %s",
              code, out);
        check(!kept("micprof", v, sizeof v), "...the name forgotten");
        code = web("POST", "/api/flexprofile", "mic=", out, sizeof out);
        check(code == 200 && strstr(out, "\"mic\":\"\""), "...and again: %d", code);
        /* A card that does not take it: kept until a restart, and said so. */
        setenv("FLEXHOST_KV_UNSAVED", "1", 1);
        code = web("POST", "/api/flexprofile", "mic=VFO-Knob", out, sizeof out);
        unsetenv("FLEXHOST_KV_UNSAVED");
        check(code == 200 && strstr(out, "\"ok\":true") && strstr(out, "\"mic\":\"VFO-Knob\"") &&
              strstr(out, "\"warn\":\"Kept until the knob restarts"), "the card did not take it: said so (%d %s)",
              code, out);
        check(fh_logged("(not on the card)"), "...and in the log");
        ms(2500);
        check(said_about_profiles() == 0, "nothing said to the radio about any of it: %d", said_about_profiles());
        check(radio_changes() == before, "...nor anything else sent for it: %d, then %d", before, radio_changes());
        check(st()->link == RADIO_LINK_READY && mock_count("|client gui") == 1, "the session as it was");
        check(fh_log_count("the knob sends the radio nothing about it") == 9,
              "the log: each save said a note, nothing sent: %d", fh_log_count("the knob sends the radio nothing about it"));
        check(fh_log_count("Default FHM-1") == 0, "...and never the note's text: %d", fh_log_count("Default FHM-1"));
    } else if (!strcmp(sc, "micdrop")) {
        check(wait_mock("dropped the knob's connection", 9000), "the connection dropped");
        int k = 0;
        while ((mock_count("|client gui") < 2 || st()->link != RADIO_LINK_READY) && k < 12000) { ms(100); k += 100; }
        ms(3000);
        check(mock_count("|client gui") == 2 && st()->link == RADIO_LINK_READY, "a new session");
        check(said_about_profiles() == 0, "neither session said a word of profiles: %d", said_about_profiles());
        check(page_has("\"mic\":\"VFO-Knob\""), "the page: the name as it was (%s)", s_page);
    } else if (!strcmp(sc, "micbound")) {
        check(mock_has("|client bind client_id=11111111-2222-4333-8444-555555555555"), "the dial for thinkstation");
        ms(2500);
        char out[8192], v[64];
        const int code = web("POST", "/api/flexprofile", "mic=Default", out, sizeof out);
        check(code == 200 && strstr(out, "\"mic\":\"Default\""), "the page sets a name meanwhile: %d %s", code, out);
        check(kept("micprof", v, sizeof v) && !strcmp(v, "Default"), "...kept");
        ms(2000);
        check(said_about_profiles() == 0, "its profiles left alone: %d", said_about_profiles());
    } else if (!strcmp(sc, "micair")) {
        check(wait_mock("another station back on receive", 6000), "another station's over, at the start");
        ms(2500);
        check(said_about_profiles() == 0, "nothing said about profiles: %d", said_about_profiles());
    } else if (!strcmp(sc, "micold") || !strcmp(sc, "micnover")) {
        ms(4000);
        check(said_about_profiles() == 0 && !mock_has("|info"), "nothing asked, nothing said: %d",
              said_about_profiles());
        check(st()->link == RADIO_LINK_READY && mock_count("|client gui") == 1, "the session carries on");
    } else if (!strcmp(sc, "micbadkept")) {
        check(page_has("\"ok\":true") && page_has("\"mic\":\"\"") && !page_has("Kn*ob"),
              "a name no profile has: left out, the radio's default shown (%s)", s_page);
        check(fh_logged("none a FlexRadio profile has: left out"), "...and said so in the log");
        ms(2000);
        check(said_about_profiles() == 0, "nothing said: %d", said_about_profiles());
    } else if (!strcmp(sc, "micstatus")) {
        check(wait_mock("profile mic current=VFO-Knob said", 6000), "the radio said its MIC profiles, twice");
        ms(1500);
        check(said_about_profiles() == 0, "nothing said back: %d", said_about_profiles());
        check(page_has("\"mic\":\"VFO-Knob\"") && !page_has("Default FHM-1") && !page_has("current"),
              "the page: the name kept, nothing of the radio's (%s)", s_page);
        check(st()->link == RADIO_LINK_READY && mock_count("|client gui") == 1, "the session carries on");
    } else if (!strcmp(sc, "other")) {
        radio_memory_mode(true);
        ms(500);
        dump("mem");
        other_station(port, "slice set 0 RF_frequency=7.150000");
        ms(1500);
        dump("after other");
        check(fh_logged("elsewhere: memory mode left"), "tuned elsewhere: memory mode left");
    }
    if (!strcmp(sc, "xvtr6700")) {
        check(wait_bands(3, 6000), "a FLEX-6700, heard: its 2 m and two transverters offered");
        bands_dump("6700");
        check(band_is(0, "2m", 144200000, true) && !s_b[0].shared, "...its own 2 m, at 144.200");
        check(band_is(1, "1296", 1296000000LL, false) && band_is(2, "10G", 10368000000LL, false),
              "...1296 and 10G, by frequency, not the one SmartSDR calls not valid");
        check(fh_logged("FLEX-6700"), "...the model in the log");
        const uint32_t seq0 = flex_bands_seq();
        const long from = mock_len();
        const uint32_t permit_hf = st()->permit;
        check(permit_hf & PERMIT_BAND, "on 20 m the knob may key, as ever (permit 0x%03lx)", (unsigned long)permit_hf);
        /* HF and 6 m: as ever, the dial stops at 54 MHz. */
        go(53999000);
        turn(5, 1000);
        check(wait_f(54000000, 1000) && mock_has("slice tune 0 54.000000") && !mock_has("slice tune 0 54.001"),
              "6 m: the dial stops at 54.000, as ever (%lld)", (long long)st()->f_display);
        /* The 6700's 2 m, by the chooser, and the dial on it. */
        go(144200000);
        check(wait_f(144200000, 1000) && mock_has("slice tune 0 144.200000") && mock_has("band: 2"),
              "2 m chosen: 144.200, the radio on its own 2 m");
        check(!strcmp(band_now(), ""), "...no transverter's name: '%s'", band_now());
        turn(10, 1000);
        check(wait_f(144210000, 1000) && mock_has("slice tune 0 144.210000"),
              "the dial on 2 m: 144.210, not back to 54 MHz (%lld)", (long long)st()->f_display);
        go(164999000);
        turn(5, 1000);
        check(wait_f(165000000, 1000) && !mock_has("slice tune 0 165.001"),
              "...stops at 165.000, the receiver's top (%lld)", (long long)st()->f_display);
        check(!(st()->permit & PERMIT_BAND) && !strcmp(s.tx_why, "LISTEN ONLY"),
              "...and the knob does not key there: '%s'", s.tx_why);
        /* A transverter, by the chooser: its RF, the radio on it. */
        go(1296000000);
        check(wait_f(1296000000, 1000) && mock_has("slice tune 0 1296.000000") && wait_band_now("1296", 1000),
              "1296 chosen: 1296.000, the radio on the transverter '%s'", band_now());
        turn(1, 1000);
        check(wait_f(1296001000, 1000) && mock_has("slice tune 0 1296.001000"), "the dial on it: 1296.001");
        go(1299999000);
        turn(1, 1000);
        check(wait_f(1300000000, 1000) && mock_has("slice tune 0 1300.000000"), "...up to its edge, 1300.000");
        const uint32_t notes = st()->note_seq;
        turn(1, 1000);
        check(mock_has("slice tune: 1300.001000 MHz refused") && wait_f(1300000000, 1500),
              "...past it refused, and the dial back on 1300.000 (%lld)", (long long)st()->f_display);
        check(st()->note_seq != notes && !strcmp(s.note, "OUT OF RANGE"), "...said: '%s'", s.note);
        /* A gap between bands: refused, the dial back. */
        go(2000000000LL);
        check(mock_has("slice tune: 2000.000000 MHz refused") && wait_f(1300000000, 1500),
              "2000 MHz, on no band: refused, the dial back on 1300.000 (%lld)", (long long)st()->f_display);
        /* 10 GHz, to the Hz. */
        go(10368100000LL);
        check(wait_f(10368100000LL, 1000) && mock_has("slice tune 0 10368.100000") && wait_band_now("10G", 1000),
              "10G chosen at 10368.100: exactly, '%s'", band_now());
        radio_set_step(100);
        turn(1, 100);
        check(wait_f(10368100100LL, 1000) && mock_has("slice tune 0 10368.100100"), "...and 100 Hz up: 10368.100100");
        /* Past the face's last digit: nothing asked. */
        const int sent = mock_count("|slice tune");
        go(100000000000LL);
        check(mock_count("|slice tune") == sent && (long long)st()->f_display == 10368100100LL,
              "100 GHz, past the face: nothing sent, the dial where it was");
        const int tunes = only_tunes(from, 0);
        check(tunes > 0, "every command for all of it a `slice tune 0` (%d)", tunes);
        /* No key on a transverter, nor a tune carrier, nor a tuner. */
        const long before_key = mock_len();
        const uint32_t refusals = st()->ptt_refusals;
        radio_ptt_key();
        ms(300);
        radio_tune();
        ms(300);
        radio_atu_tune();
        ms(300);
        const radio_status_t *k = st();               /* (read before the message is) */
        check(k->ptt_refusals >= refusals + 2 && !strcmp(k->tx_why, "LISTEN ONLY"),
              "on 10G the knob refuses its key and its tune carrier: %u refusals, '%s'",
              (unsigned)(k->ptt_refusals - refusals), k->tx_why);
        check(only_tunes(before_key, 0) == 0, "...and sends nothing for them");
        check(fh_logged("PTT REFUSED") && fh_logged("listens only"), "...said in the log");
        /* Back to 20 m: as ever. */
        go(14100000);
        check(wait_f(14100000, 1000) && wait_band_now("", 1000), "back to 20 m, no transverter");
        check(st()->permit == permit_hf, "...the knob's permits as they were on 20 m (0x%03lx)", (unsigned long)s.permit);
        check(flex_bands_seq() == seq0 && bands() == 3, "the list the same all along");
        never_keyed();
    } else if (!strcmp(sc, "xvtr6600")) {
        check(wait_log("FLEX-6600", 6000), "a FLEX-6600, heard");
        ms(1500);
        check(bands() == 0, "nothing offered beyond its HF and 6 m: %d", s_nb);
        const long from = mock_len();
        const long long f0 = (long long)st()->f_display;
        go(144200000);
        check(mock_has("slice tune: 144.200000 MHz refused") && wait_f(f0, 1500),
              "2 m asked of a 6600: refused, the dial back on %lld (%lld)", f0, (long long)st()->f_display);
        check(!strcmp(st()->note, "OUT OF RANGE"), "...said: '%s'", s.note);
        turn(10, 100);
        check(wait_f(f0 + 1000, 1000), "20 m: the dial as ever (%lld)", (long long)st()->f_display);
        go(53990000);
        turn(20, 1000);
        check(wait_f(54000000, 1000) && !mock_has("slice tune 0 54.001"), "6 m: stops at 54.000 as ever");
        check(only_tunes(from, 0) > 0, "nothing but `slice tune 0` for it");
        never_keyed();
    } else if (!strcmp(sc, "xvtrlive")) {
        check(wait_bands(2, 6000), "a FLEX-6600 with 1296 and 10G");
        bands_dump("before");
        const uint32_t seq0 = flex_bands_seq();
        go(1296100000);
        check(wait_f(1296100000, 1000) && wait_band_now("1296", 1000), "on 1296.100, the transverter 1296");
        check(wait_mock("transverter 1 no longer valid", 8000), "one added, one removed, one made not valid");
        ms(500);
        bands_dump("after");
        check(s_nb == 1 && band_is(0, "2400", 2400000000LL, false) && flex_bands_seq() != seq0,
              "the list follows: 2400 alone");
        check((long long)st()->f_display == 1296100000, "the slice where the radio has it: %lld",
              (long long)s.f_display);
        turn(1, 1000);
        check(mock_has("slice tune: 1296.101000 MHz refused") && wait_f(1296100000, 1500),
              "the dial past what the radio has now: refused, back on 1296.100");
        never_keyed();
    } else if (!strcmp(sc, "xvtrjunk")) {
        ms(3000);
        bands_dump("junk");
        check(st()->link == RADIO_LINK_READY, "the link as it was");
        check(s_nb == 11, "what makes sense offered, the rest not: %d", s_nb);
        check(band_is(0, "144A", 144000000, false) && s_b[0].shared, "two on 144: once, shared");
        bool vl = false, nameless = false;
        for (int i = 0; i < s_nb; i++) {
            if (!strcmp(s_b[i].name, "VERYLON") && s_b[i].hz == 903000000) vl = true;
            if (!strcmp(s_b[i].name, "2304") && s_b[i].hz == 2304000000LL) nameless = true;
        }
        check(vl && nameless, "a name cut to fit; one with none, by its MHz");
        check(fh_logged("more transverters than the knob keeps"), "too many: said");
        never_keyed();
    } else if (!strcmp(sc, "xvtrdrop")) {
        check(wait_bands(3, 6000), "a FLEX-6700 with two transverters");
        go(1296000000);
        check(wait_band_now("1296", 1500), "on 1296");
        check(wait_mock("dropped the knob's connection", 9000), "the connection dropped");
        int k = 0;
        while ((mock_count("|client gui") < 2 || st()->link != RADIO_LINK_READY) && k < 12000) { ms(100); k += 100; }
        check(mock_count("|client gui") == 2 && st()->link == RADIO_LINK_READY, "a new session");
        check(mock_count("|sub xvtr all") == 2, "the transverters asked again");
        check(wait_bands(1, 6000), "the list afresh: %d", bands());
        bands_dump("new session");
        check(band_is(0, "1296", 1296000000LL, false), "...1296 alone: no 2m on the FLEX-6600 there now, no 10G");
        check(wait_band_now("1296", 1500) && wait_f(1296000000, 1500), "the slice on 1296, as the radio says");
        never_keyed();
    } else if (!strcmp(sc, "xvtrbound")) {
        check(mock_has("|client bind client_id=11111111-2222-4333-8444-555555555555"), "the dial for thinkstation");
        check(wait_bands(2, 6000), "a FLEX-6700 with 1296");
        const long from = mock_len();
        go(1296000000);
        check(wait_f(1296000000, 1000) && mock_has("slice tune 0 1296.000000") && wait_band_now("1296", 1500),
              "its slice on 1296: '%s'", band_now());
        turn(2, 1000);
        check(wait_f(1296002000, 1000), "the dial on it");
        check(only_tunes(from, 0) > 0, "the station's slice 0 alone tuned");
        check(!mock_has("|slice create") && !mock_has("|display panafall create"), "no slice, no panadapter of our own");
        never_keyed();
    } else if (!strcmp(sc, "xvtrother")) {
        check(wait_bands(2, 6000), "a FLEX-6700 with 1296");
        const long from = mock_len();
        other_station(port, "slice tune 0 1296.100000");
        check(wait_f(1296100000, 3000) && wait_band_now("1296", 1500),
              "another station put the slice on 1296.100: the dial follows, '%s'", band_now());
        turn(1, 1000);
        check(wait_f(1296101000, 1000) && mock_has("slice tune 0 1296.101000") && !mock_has("slice tune 0 54.000000"),
              "the dial on from there: 1296.101, not 54 MHz (%lld)", (long long)st()->f_display);
        check(only_tunes(from, 0) > 0, "nothing but `slice tune 0` sent");
        never_keyed();
    }
    if (xvtr_scenario(sc))
        check(mock_count("|sub xvtr all") == mock_count("|client gui") + mock_count("|client bind"),
              "the transverters asked once a session, read only: %d", mock_count("|sub xvtr all"));
    /* Every scenario: the page's endpoints as the firmware composes them --
     * SmartLink's four and discovery's one (stood in for by stubs.c, as
     * many as smartlink.c and discovery.c have), then the MIC profile
     * note's two -- each in radio_web_endpoints()' eight, none left out. */
    {
        const httpd_uri_t *u;
        const size_t n = radio_web_endpoints(&u);
        check(n == 7 && !strcmp(u[5].uri, "/api/flexprofile") && u[5].method == HTTP_GET &&
              !strcmp(u[6].uri, "/api/flexprofile") && u[6].method == HTTP_POST,
              "the page's endpoints: SmartLink's 4, discovery's 1 and the MIC note's 2, none left out: %zu", n);
    }
    /* Every scenario: nothing about profiles, or what the radio transmits
     * with, sent -- and in the MIC profile's, nothing amiss at all. */
    check(said_about_profiles() == 0, "never a profile, info, transmit set or mic command: %d",
          said_about_profiles());
    if (mic_scenario(sc)) check(!mock_has("!!!"), "the mock saw nothing amiss");
    printf("%d failed\n", s_fails);
    fflush(stdout);
    _exit(s_fails ? 1 : 0);
}
