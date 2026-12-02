/* PSG attenuation bookkeeping: a level rewrite moves the chip latch,
 * so the score's tone or volume latch is restored after a fade update. */
#ifndef FADE_STEPS
#define FADE_STEPS 16
#endif

static unsigned char fade_level;

/* ---- SN76489 family ---- */
static unsigned char psgf_att[4] = {15, 15, 15, 15};
static unsigned char psgf_seen;     /* channels whose level the score set */
static unsigned int psgf_period[3];
static signed char psgf_latch = -1;

static unsigned char psgf_scaled(unsigned char att)
{
    unsigned int a = att + fade_level;
    return (unsigned char)(a > 15 ? 15 : a);
}

/* Filter one PSG byte the score writes: track state, return the byte to
 * send (volume latches carry the fade). */
static unsigned char psgf_byte(unsigned char v)
{
    if (v & 0x80) {
        psgf_latch = (signed char)((v >> 4) & 7);
        if (psgf_latch & 1) {
            psgf_att[psgf_latch >> 1] = v & 15;
            psgf_seen |= 1 << (psgf_latch >> 1);
            return (unsigned char)((v & 0xf0) | psgf_scaled(v & 15));
        }
        if (psgf_latch < 6)
            psgf_period[psgf_latch >> 1] = (psgf_period[psgf_latch >> 1] & 0x3f0) | (v & 15);
    } else if (psgf_latch >= 0 && psgf_latch < 6 && !(psgf_latch & 1))
        psgf_period[psgf_latch >> 1] = (psgf_period[psgf_latch >> 1] & 15) | ((v & 0x3f) << 4);
    return v;
}

/* Apply a new fade level now; write() sends one PSG byte. */
static void psgf_apply(unsigned char level, void (*write)(unsigned char))
{
    unsigned int ch;
    if (level == fade_level)
        return;
    fade_level = level;
    for (ch = 0; ch < 4; ++ch)
        if (psgf_seen & (1 << ch))
            write((unsigned char)(0x90 | (ch << 5) | psgf_scaled(psgf_att[ch])));
    /* Put the chip's latch back where the score left it. */
    if (psgf_latch >= 0 && psgf_latch < 6 && !(psgf_latch & 1))
        write((unsigned char)(0x80 | (psgf_latch << 4) |
                              (psgf_period[psgf_latch >> 1] & 15)));
    else if (psgf_latch >= 0 && (psgf_latch & 1))
        write((unsigned char)(0x80 | (psgf_latch << 4) |
                              psgf_scaled(psgf_att[psgf_latch >> 1])));
}



/* Forget the previous track's shadows (the direct player reuses them). */
static void fade_reset(void)
{
    fade_level = 0;
    memset(psgf_att, 15, sizeof(psgf_att));
    memset(psgf_period, 0, sizeof(psgf_period));
    psgf_latch = -1;
    psgf_seen = 0;
}
