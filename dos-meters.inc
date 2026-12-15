/* Optional direct text feedback. Only page zero in BIOS colour text modes.
 * The one borrowed row is restored before DOS output resumes. */
static unsigned meter_saved[80];
static unsigned char meter_last[4], meter_mode, meter_cols, meter_pitch;
static unsigned char meter_wanted;
static volatile unsigned __far *meter_row;

static int meter_screen(void)
{
    const volatile unsigned char __far *bda = MK_FP(0x40, 0);
    return bda[0x49] == meter_mode && !bda[0x62] &&
           bda[0x4a] == meter_cols && !bda[0x4b] &&
           !bda[0x4e] && !bda[0x4f];
}

static void meter_start(void)
{
    const volatile unsigned char __far *bda = MK_FP(0x40, 0);
    unsigned i;
    meter_live = 0;
    if (!meter_wanted)
        return;
    meter_mode = bda[0x49];
    meter_cols = meter_mode < 2 ? 40 : 80;
    if (meter_mode > 3 || !meter_screen()) {
        puts("Meters skipped: use page-zero 40/80-column colour text.");
        return;
    }
    meter_pitch = meter_cols / 4;
    meter_row = MK_FP(0xb800, 21U * meter_cols * 2U);
    for (i = 0; i < meter_cols; ++i) {
        meter_saved[i] = meter_row[i];
        meter_row[i] = 0x0720;
    }
    for (i = 0; i < (speaker ? 1U : 4U); ++i)
        meter_row[i * meter_pitch] = (unsigned)(0x0f00 |
            (speaker ? 'S' : "123N"[i]));
    memset(meter_last, 0, sizeof(meter_last));
    meter_due = 0;
    meter_live = 1;
}

static void meter_poll(long elapsed)
{
    unsigned ch, n, j, start;
    static const unsigned inks[] = {0x0bdb, 0x0adb, 0x0edb, 0x0ddb};

    if (!meter_screen()) {
        meter_live = 0;
        return;
    }
    meter_due = elapsed + 50000L;
    for (ch = 0; ch < (speaker ? 1U : 4U); ++ch) {
        if (speaker)
            n = speaker_voice < 0 ? 0U : 15U - psgf_att[speaker_voice];
        else
            n = 15U - psgf_att[ch];
        if (meter_cols == 40)
            n = (n + 1U) / 2U;
        if (n == meter_last[ch])
            continue;
        start = ch * meter_pitch + 1U;
        for (j = meter_last[ch]; j < n; ++j)
            meter_row[start + j] = inks[ch];
        for (j = n; j < meter_last[ch]; ++j)
            meter_row[start + j] = 0x0720;
        meter_last[ch] = (unsigned char)n;
    }
}

static void meter_stop(void)
{
    unsigned i;
    if (meter_live && meter_screen())
        for (i = 0; i < meter_cols; ++i)
            meter_row[i] = meter_saved[i];
    meter_live = 0;
}
