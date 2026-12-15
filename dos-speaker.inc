/* Monophonic fall-back for already validated single-chip Tandy VGMs.
 * Share the fade module's decoded tone/volume shadows. Only choose a
 * voice when time advances, never between a latch and its data byte. */
static unsigned char speaker, speaker_dirty, speaker_used, speaker_gate;
static unsigned speaker_divisor;
static int speaker_voice;

static void speaker_update(void)
{
    int i, best;
    unsigned d;
    unsigned char att;

    speaker_dirty = 0;
    best = speaker_voice;
    if (best >= 0 && (!psgf_period[best] || psgf_att[best] == 15))
        best = -1;
    att = best < 0 ? 15 : psgf_att[best];
    for (i = 0; i < 3; ++i) {
        if (psgf_period[i] && psgf_att[i] < att) {
            best = i;
            att = psgf_att[i];
        }
    }
    speaker_voice = best;
    /* PIT = NTSC clock / 3. PSG frequency = NTSC clock / (32*N).
     * Round to nearest; 32*1023+1 fits a 16-bit unsigned integer. */
    d = best < 0 ? 0 : (psgf_period[best] * 32U + 1U) / 3U;
    if (d == speaker_divisor)
        return;
    speaker_divisor = d;
    if (!d) {
        outp(0x61, inp(0x61) & 0xfc);
        return;
    }
    outp(0x43, 0xb6);
    outp(0x42, d & 0xff);
    outp(0x42, d >> 8);
    outp(0x61, inp(0x61) | 3);
    speaker_used = 1;
}

static void speaker_stop(void)
{
    if (speaker_used)
        outp(0x61, (inp(0x61) & 0xfc) | speaker_gate);
}
