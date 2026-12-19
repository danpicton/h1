/* CHAN MULTI (the MIDI page's CHAN turned past 16): MIDI channel N plays instrument N, on the algorithm it is on,
 * whatever is in hand, so a DAW plays sixteen instruments over one USB cable. On the core alone. Run by
 * tests/run_tests.sh.
 *
 *   notes      each channel on its own instrument, at the same time, beside what the keys play; a note-off ends
 *              only its own channel's note; changing the instrument in hand leaves them sounding
 *   only play  nothing of it is recorded, nothing goes through the ARP or HOLD, nothing is sent back out
 *   per channel  CC 20-23 the channel's instrument's knobs, BEND, WHEEL and PEDAL each channel's own, CC 123
 *              that channel's notes
 *   MIDI out   on the channel of the instrument in hand; a note-off on the channel its note-on went out on
 *   saved      in the state's spare bytes; what 0.4.0 does not know reads as ALL there */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/internal.h"
#include "../core/h1.h"

static uint32_t ms;
static int fails, checks;
static int32_t peak;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

enum { COZY, ORBIT, KOI, HAUNT, TIDE, PIP, BONK, URCHIN, TWANG, LAVA, KNOT, INK, BARD, TURBO, TILT, PLUNK };

static void go(int msec)
{
    static int32_t out[512];
    int blocks = msec * 441 / 2560 + 1, i, j;
    for (i = 0; i < blocks; i++) {
        h1_render(out, 256);
        for (j = 0; j < 512; j++) {
            int32_t a = out[j] < 0 ? -out[j] : out[j];
            if (a > peak) peak = a;
        }
        if (i % 3 == 0)
            h1_frame(ms += 17);
    }
}
static void inst(int i) { h1_encoder(H1_ENC_PRESET, i - h1_instrument()); go(600); }

/* the gated voice of a note on a channel's instrument: -1 none */
static int on_ch(int ch, int note)
{
    int v;
    for (v = 0; v < NVOICE; v++)
        if (voices[v].stage && voices[v].gate && voices[v].mch == ch + 1 && voices[v].note == note)
            return v;
    return -1;
}
static int gated(void)
{
    int v, n = 0;
    for (v = 0; v < NVOICE; v++)
        n += voices[v].stage && voices[v].gate;
    return n;
}

static uint8_t sent[64][3];
static int nsent;
static void out_fn(uint8_t s, uint8_t a, uint8_t b)
{
    if (nsent < 64) {
        sent[nsent][0] = s;
        sent[nsent][1] = a;
        sent[nsent][2] = b;
        nsent++;
    }
}

int main(void)
{
    int v;
    h1_init(44100);
    h1_midi_out(out_fn);
    go(300);
    inst(COZY);
    opt[OPT_CHAN] = CHAN_MULTI;
    opt_pack();

    /* ---- each channel its own instrument ---- */
    h1_midi(0x94, 60, 100);                      /* channel 5: TIDE */
    h1_midi(0x9B, 64, 90);                       /* channel 12: INK */
    h1_midi(0x90, 67, 80);                       /* channel 1: COZY */
    go(100);
    v = on_ch(4, 60);
    CHECK(v >= 0 && PART_INST(voices[v].part) == TIDE, "channel 5 plays TIDE, with COZY in hand");
    CHECK(v >= 0 && voices[v].vel == 100, "at its velocity");
    v = on_ch(11, 64);
    CHECK(v >= 0 && PART_INST(voices[v].part) == INK, "channel 12 plays INK");
    v = on_ch(0, 67);
    CHECK(v >= 0 && PART_INST(voices[v].part) == COZY, "channel 1 plays COZY");
    CHECK(gated() == 3, "three notes on three instruments at once");
    st.ip[KNOT].algo = 3;
    h1_midi(0x9A, 72, 100);                      /* channel 11: KNOT, on the algorithm it is on */
    go(60);
    v = on_ch(10, 72);
    CHECK(v >= 0 && voices[v].part == PART(KNOT, 3), "a channel's instrument on the algorithm it is on");
    h1_midi(0x8A, 72, 0);
    peak = 0;
    go(200);
    CHECK(peak > 1000, "and they are heard");

    h1_midi(0x84, 64, 0);                        /* channel 5, the note INK plays on 12 */
    go(60);
    CHECK(on_ch(11, 64) >= 0, "a note-off on another channel does not end it");
    h1_midi(0x8B, 64, 0);
    go(60);
    CHECK(on_ch(11, 64) < 0 && on_ch(4, 60) >= 0, "its own channel's does, and only it");

    h1_key(5, 1);                                /* the keys play the instrument in hand beside them */
    go(60);
    CHECK(gated() == 3, "a key beside them");
    inst(ORBIT);
    CHECK(on_ch(4, 60) >= 0 && on_ch(0, 67) >= 0, "another instrument in hand: the channels' notes go on");
    h1_key(5, 0);
    go(60);
    CHECK(on_ch(4, 60) >= 0 && on_ch(0, 67) >= 0, "a key let go: the channels' notes go on");
    h1_midi(0x94, 60, 0);                        /* (a note-on at velocity 0 is a note-off) */
    h1_midi(0x80, 67, 0);
    go(400);
    CHECK(gated() == 0, "all let go");

    /* ---- only played: not recorded, not the ARP, not HOLD, not sent out ---- */
    nsent = 0;
    h1_button(H1_BTN_REC, 1);                    /* the loop armed: a key would start a take */
    go(40);
    h1_button(H1_BTN_REC, 0);
    go(40);
    h1_midi(0x92, 60, 100);
    go(200);
    h1_midi(0x82, 60, 0);
    go(100);
    CHECK(eng_loop_used() == 0, "a channel's note is not recorded");
    CHECK(nsent == 0, "nor sent back out");
    h1_button(H1_BTN_REC, 1);                    /* (disarmed) */
    go(40);
    h1_button(H1_BTN_REC, 0);
    go(40);
    st.ip[KOI].arp[0] = 1;
    st.keys[3] = 1;                              /* HOLD ON */
    h1_midi(0x92, 62, 100);
    go(100);
    h1_midi(0x82, 62, 0);
    go(600);
    CHECK(gated() == 0, "HOLD and the ARP leave a channel's notes alone");
    st.ip[KOI].arp[0] = 0;
    st.keys[3] = 0;
    go(100);

    /* ---- per channel ---- */
    {
        uint8_t k0 = KNOBS_NOW(ORBIT)[1];
        h1_midi(0xB6, 21, 127);                  /* channel 7: BONK's second knob */
        CHECK(KNOBS_NOW(BONK)[1] == 100, "CC 21 on channel 7: BONK's second knob");
        CHECK(KNOBS_NOW(ORBIT)[1] == k0, "not the one in hand's");
    }
    h1_midi(0xE3, 127, 127);
    CHECK(eng_mbend[HAUNT] == 0.0f, "BEND OFF: nothing");
    opt[OPT_BEND] = 1;
    h1_midi(0xE3, 127, 127);
    CHECK(eng_mbend[HAUNT] > 1.99f && eng_mbend[HAUNT] <= 2.0f, "BEND 2 on channel 4: HAUNT up two");
    CHECK(eng_mbend[ORBIT] == 0.0f && eng_bend == 0.0f, "nothing else bends");
    h1_midi(0xE3, 0, 64);
    opt[OPT_WHEEL] = 1;
    h1_midi(0xB8, 1, 127);
    CHECK(eng_mwheel[TWANG] == 1.0f && eng_mwheel[ORBIT] == 0.0f && eng_wheel == 0.0f, "the mod wheel: channel 9's");
    h1_midi(0xB8, 1, 0);

    opt[OPT_PEDAL] = 1;
    h1_midi(0xB1, 64, 127);                      /* channel 2's pedal down */
    h1_midi(0x91, 60, 100);
    h1_midi(0x92, 60, 100);
    go(60);
    h1_midi(0x81, 60, 0);
    h1_midi(0x82, 60, 0);
    go(100);
    CHECK(on_ch(1, 60) >= 0, "PEDAL: channel 2's note goes on with its pedal down");
    CHECK(on_ch(2, 60) < 0, "channel 3's, with no pedal, ends");
    h1_midi(0xB1, 64, 0);
    go(100);
    CHECK(on_ch(1, 60) < 0, "its pedal up: it ends");

    h1_midi(0x91, 60, 100);
    h1_midi(0x92, 61, 100);
    go(60);
    h1_midi(0xB1, 123, 0);
    go(60);
    CHECK(on_ch(1, 60) < 0 && on_ch(2, 61) >= 0, "CC 123 on channel 2: only its notes");
    h1_midi(0xB2, 123, 0);
    go(400);
    CHECK(gated() == 0, "and on channel 3, its");

    /* ---- MIDI out: the channel of the instrument in hand ---- */
    inst(TIDE);
    nsent = 0;
    h1_key(5, 1);
    go(60);
    CHECK(nsent >= 1 && sent[0][0] == 0x94, "a key goes out on channel 5, TIDE's");
    inst(PIP);
    nsent = 0;
    h1_key(5, 0);
    go(60);
    CHECK(nsent >= 1 && sent[nsent - 1][0] == 0x84, "its note-off on 5 too, with PIP in hand since");
    nsent = 0;
    h1_key(7, 1);
    go(60);
    h1_key(7, 0);
    go(60);
    CHECK(nsent >= 2 && sent[0][0] == 0x95 && sent[1][0] == 0x85, "a key now: channel 6, PIP's");
    CHECK(h1_midi_channel() == 17, "h1_midi_channel: MULTI is 17");

    /* ---- program change: the channel's instrument's algorithm ---- */
    h1_midi(0xCA, 5, 0);                         /* channel 11, program 6: KNOT's sixth */
    go(20);
    CHECK(st.ip[KNOT].algo == 5, "program change sets the channel's instrument's algorithm");
    h1_midi(0x9A, 60, 100);
    go(60);
    v = on_ch(10, 60);
    CHECK(v >= 0 && voices[v].part == PART(KNOT, 5), "and its notes play on it");
    h1_midi(0x8A, 60, 0);
    go(300);
    h1_midi(0xCA, 8, 0);                         /* program 9: KNOT has no ninth */
    h1_midi(0xCA, 100, 0);
    go(20);
    CHECK(st.ip[KNOT].algo == 5, "a program past its algorithms is ignored");
    h1_midi(0xC9, 8, 0);                         /* channel 10, program 9: LAVA's ninth, HOOVER */
    go(20);
    CHECK(st.ip[LAVA].algo == 8, "LAVA takes program 9");
    CHECK(h1_instrument() == PIP && st.ip[PIP].algo != 2, "(PIP in hand)");
    h1_midi(0xC5, 2, 0);                         /* channel 6: the instrument in hand */
    go(20);
    CHECK(st.ip[PIP].algo == 2 && h1_instrument() == PIP, "the one in hand too, and it stays in hand");
    h1_midi(0xC5, 0, 0);
    go(20);
    CHECK(st.ip[PIP].algo == 0, "program 1: the first");
    CHECK(st.ip[KNOT].algo == 5 && st.ip[LAVA].algo == 8, "each channel its own");

    /* ---- saved ---- */
    opt_pack();
    opt[OPT_CHAN] = 0;
    opt_unpack();
    CHECK(opt[OPT_CHAN] == CHAN_MULTI, "saved and read back");
    st.rsv[0] = (uint8_t)((st.rsv[0] & ~31u) | 18u);
    opt_unpack();
    CHECK(opt[OPT_CHAN] == 0, "past MULTI reads as ALL");

    /* ---- off again: as before ---- */
    opt[OPT_CHAN] = 0;
    opt_pack();
    inst(COZY);
    h1_midi(0x94, 60, 100);
    go(60);
    v = -1;
    for (int i = 0; i < NVOICE; i++)
        if (voices[i].stage && voices[i].gate)
            v = i;
    CHECK(v >= 0 && PART_INST(voices[v].part) == COZY && !voices[v].mch, "CHAN ALL: channel 5 plays the one in hand");
    h1_midi(0x84, 60, 0);
    go(300);
    CHECK(gated() == 0, "and lets go");
    h1_midi(0xC9, 2, 0);
    h1_midi(0xC0, 3, 0);
    go(20);
    CHECK(st.ip[LAVA].algo == 8 && st.ip[COZY].algo != 3, "CHAN ALL: program change does nothing");

    printf("multi: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
