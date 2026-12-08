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
#include "kvstore.h"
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
/* Where a needle first is in the mock's log: its offset, or -1. */
static long mock_at(const char *needle)
{
    const char *t = mock_text(), *p = strstr(t, needle);
    return p ? (long)(p - t) : -1;
}

static radio_status_t s;
static radio_status_t *st(void) { radio_get_status(&s); return &s; }
static void ms(int n) { usleep((useconds_t)n * 1000); }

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
    if (!strcmp(sc, "micbound")) {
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
        check(mock_at("slice tune 0 14.074000") >= 0 &&
              mock_at("slice tune 0 14.074000") < mock_at("C27|slice set 0 repeater_offset_dir=simplex"),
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
