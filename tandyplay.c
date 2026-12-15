/* Streaming SN76489-family PSG player for the Tandy 1000 EX sound chip
 * at port C0h under plain real-mode DOS. The score is validated in full
 * before any sound-chip access; see stream.inc for the streaming core. */
#define MAX_FILE (512UL * 1024UL)
#define MAX_SAMPLES (600UL * 44100UL)
static unsigned char meter_live;
static long meter_due;
static void meter_poll(long elapsed);
#include "stream.inc"
#include "fade.inc"
#include "dos-speaker.inc"
#include "dos-meters.inc"

static unsigned char touched;
static int latched = -1;

static void psg_write(unsigned char v)
{
    if (speaker)
        speaker_dirty = 1;
    else
        dos_psg_write(v);
}

static int tandy_rom(void)
{
    const unsigned char __far *rom = MK_FP(0xf000, 0);
    /* Family fingerprint, the same one the direct player uses. */
    return rom[0xc000U] == 0x21 && rom[0xfffeU] == 0xff;
}

static long chip_next_event(long elapsed)
{
    (void)elapsed;
    if (speaker_dirty)
        speaker_update();
    return NO_EVENT;
}

/* The chip keeps its latch across the loop seam. If the first PSG byte
 * after the loop point is a data byte, its target is the latch at the end
 * of the song, so the loop replays only when that matches the latch the
 * data byte was checked against. */
static int loop_latch = -1;
static unsigned char loop_first_pending, loop_data_first;

static void chip_fade(unsigned char level)
{
    psgf_apply(level, psg_write);
}

static void chip_loop_state(int restore)
{
    if (restore) {
        latched = loop_latch;
    } else {
        loop_latch = latched;
        loop_first_pending = 1;
    }
}

/* Only 0x50 writes. A data byte must follow a tone-frequency latch; the
 * noise and volume registers take their value in the latch byte. */
static int chip_command(int cmd, int fd, unsigned long end, int play)
{
    int v;
    if (cmd != 0x50)
        return 0;
    GETB(v);
    if (v < 0)
        return -1;
    if (loop_first_pending && !play) {
        loop_first_pending = 0;
        loop_data_first = !(v & 0x80);
    }
    if (v & 0x80)
        latched = (v >> 4) & 7;
    else if ((v & 0x40) || latched < 0 || (latched & 1) || latched == 6)
        return -1;
    if (play) {
        touched = 1;
        psg_write(psgf_byte((unsigned char)v));
    }
    return 1;
}

static void cleanup(void)
{
    unsigned int ch;
    if (speaker)
        speaker_stop();
    else if (touched)
        for (ch = 0; ch < 4; ++ch)
            psg_write(0x9f + (ch << 5));
}

static int tandy_score(int fd, struct vgm *g)
{
    unsigned int i, hdr;
    latched = loop_latch = -1;
    loop_first_pending = loop_data_first = 0;
    if (vgm_header(fd, g, &hdr))
        return -1;
    /* One SN76489-family chip at 3.579545 MHz with the Tandy/TI noise
     * shape (feedback 0x0006, 15-bit register, no flags). Besides the
     * chip fields, only the GD3/length/loop fields, the frame-rate hint
     * and the data offset may be set. */
    if (le32(0x0c) != 3579545UL || image[0x28] != 6 || image[0x29] ||
        image[0x2a] != 15 || image[0x2b])
        return -1;
    for (i = 0x10; i < hdr; ++i)
        if (!((i >= 0x14 && i < 0x28) || (i >= 0x28 && i < 0x2c) ||
              (i >= 0x34 && i < 0x38)) && image[i])
            return -1;
    if (vgm_body(fd, g))
        return -1;
    looping = loop_ok(g) && (!loop_data_first || latched == loop_latch);
    return 0;
}

#include "dos-modland.inc"

static int tandy_play(const char *path,int check,int pc)
{
    struct vgm g;
    int fd, result;
    stopped = touched = speaker_used = speaker_dirty = 0;
    speaker = (unsigned char)pc;
    speaker_divisor = 0;
    speaker_voice = -1;
    if (!check && !real_mode()) {
        fputs("Requires real-mode DOS; no I/O performed\n", stderr);
        return 1;
    }
    if (!check && !speaker && !tandy_rom()) {
        fputs("Tandy BIOS signature missing; no I/O performed\n", stderr);
        return 1;
    }
    fd = open(path, O_RDONLY | O_BINARY);
    if (fd < 0) { perror(path); return 1; }
    want_far = !check;    /* attempt to cache the validated command stream */
    if (tandy_score(fd, &g))
        goto invalid;
    if (check) {
        close(fd);
        puts("Valid Tandy PSG VGM");
        return 0;
    }
    close(fd);
    /* No disk or DOS work after the timer changes. The cached bytes are
     * exactly the bytes accepted by the preflight. */
    if (far_state != 2) {
        fputs("Not enough DOS memory to cache this track; no hardware writes\n", stderr);
        return 1;
    }
    looping = 0;
    if (speaker) {
        speaker_gate = (unsigned char)(inp(0x61) & 3);
        if (speaker_gate == 3) {
            far_release();
            fputs("PC speaker already in use; no hardware writes\n", stderr);
            return 1;
        }
        puts("Playing PC speaker (one tone, Esc stops)...");
    } else
        puts("Playing Tandy PSG (Esc stops)...");
    latched = -1;
    fade_reset();
    meter_start();
    clock_start();
    result = walk(-1, &g, 1);
    cleanup();
    clock_stop();
    meter_stop();
    far_release();
    if (result) {
        fputs(stopped ? "Playback stopped; muted\n" : "Playback failed; muted\n", stderr);
        return stopped ? 3 : 1;
    }
    if (speaker && !speaker_used) {
        fputs("No audible tone channels; speaker mode omits noise\n", stderr);
        return 2;
    }
    puts(speaker ? "Playback complete; speaker gate restored" :
                   "Playback complete; PSG muted");
    return 0;
invalid:
    close(fd);
    if (stopped) return 3;
    fputs("Unsupported or truncated Tandy PSG VGM; no hardware writes\n", stderr);
    return 2;
}


int main(int argc,char **argv)
{
    char input[80];
    int check;
    init_mod_helper(argv[0]);
    if(argc==4 && !stricmp(argv[3],"/METERS") &&
       (!stricmp(argv[1],"/TANDY") || !stricmp(argv[1],"/SPEAKER"))) {
        meter_wanted = 1;
        --argc;
    }
    if(argc==1) {
        for(;;) {
            puts("\nSignalDeck\n  B  Browse Modland\n  P  Play a saved track\n  S  PC speaker (Tandy VGM)\n  Q  Quit");
            printf("  M  VGM meters: %s\nChoose: ", meter_wanted ? "ON" : "OFF");
            if(!mod_line(input,sizeof(input)) || !stricmp(input,"q")) return 0;
            if(!stricmp(input,"m")) meter_wanted = !meter_wanted;
            else if(!stricmp(input,"b")) dos_modland(access(dos_mod_helper,0)==0);
            else if(!stricmp(input,"p") || !stricmp(input,"s")) {
                int pc = !stricmp(input,"s");
                printf("Saved track filename (Enter goes back): ");
                if(!mod_line(input,sizeof(input))) return 0;
                if(!pc && is_mod(input)) play_mod(input);
                else if(*input) tandy_play(input,0,pc);
            }
        }
    }
    if(argc==2 && !stricmp(argv[1],"/MODLAND")) return dos_modland(0);
    check=argc==3 && !stricmp(argv[1],"/CHECK");
    if(argc==3 && is_mod(argv[2]) && (check || !stricmp(argv[1],"/PLAY")))
        return run_mod(argv[2],check)!=0;
    if(argc==3 && (check || !stricmp(argv[1],"/TANDY")))
        return tandy_play(argv[2],check,0);
    if(argc==3 && !stricmp(argv[1],"/SPEAKER"))
        return tandy_play(argv[2],0,1);
    fputs("Run SIGNAL for the text-mode music menu.\n",stderr);
    return 2;
}
