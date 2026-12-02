/* Plain IBM-compatible DOS clock. Work at ~200 Hz during playback but
 * chain the original IRQ0 at its normal 65536-input-clock cadence.
 * We never call DOS with the faster timer installed. */
#include <bios.h>
#include <conio.h>
#include <dos.h>
#include <i86.h>

#define PIT_DIV 5966U

static unsigned int dos_flags(void);
#pragma aux dos_flags = "pushf" "pop ax" value [ax] modify exact [ax];
static unsigned int dos_msw(void);
#pragma aux dos_msw = "db 0fh,1,0e0h" value [ax] modify exact [ax];

static int real_mode(void)
{
    if ((dos_flags() & 0xf000U) == 0xf000U)
        return 1;                  /* 8086-class flags, before SMSW existed */
    return !(dos_msw() & 1);
}

static volatile unsigned long dos_ticks;
static volatile unsigned int dos_phase;
static volatile unsigned char dos_active;
static unsigned long dos_last_key_tick;
static long dos_shift;
static void (__interrupt __far *dos_old_irq0)(void);

static void __interrupt __far dos_irq0(void)
{
    unsigned int next;

    if (!dos_active)
        _chain_intr(dos_old_irq0);
    ++dos_ticks;
    next = dos_phase + PIT_DIV;
    if (next < dos_phase) {
        dos_phase = next;
        _chain_intr(dos_old_irq0);  /* old handler acknowledges the PIC */
    }
    dos_phase = next;
    outp(0x20, 0x20);
}

static void clock_start(void)
{
    dos_old_irq0 = _dos_getvect(8);
    dos_ticks = dos_phase = 0;
    dos_shift = 0;
    dos_last_key_tick = ~0UL;
    _dos_setvect(8, dos_irq0);
    _disable();
    outp(0x43, 0x34);             /* channel 0, lobyte/hibyte, mode 2 */
    outp(0x40, PIT_DIV & 0xff);
    outp(0x40, PIT_DIV >> 8);
    dos_active = 1;
    _enable();
}

static void clock_stop(void)
{
    _disable();
    dos_active = 0;
    outp(0x43, 0x36);             /* normal BIOS mode 3 and 65536 divisor */
    outp(0x40, 0);
    outp(0x40, 0);
    _enable();
    _dos_setvect(8, dos_old_irq0);
}

static long clock_now(void)
{
    unsigned long ticks;
    _disable();
    ticks = dos_ticks;
    _enable();

    if (ticks != dos_last_key_tick) {
        dos_last_key_tick = ticks;
        if (_bios_keybrd(_KEYBRD_READY)) {
            unsigned int key = _bios_keybrd(_KEYBRD_READ);
            if ((key & 0xff) == 27 || (key & 0xff) == 3)
                stopped = 1;
        }
    }
    return (long)(ticks * 5000UL) - dos_shift;
}

static void clock_shift(long secs)
{
    dos_shift += secs * 1000000L;
}

static void dos_psg_write(unsigned char value);
#pragma aux dos_psg_write = \
    "out 0c0h,al" \
    "nop" "nop" "nop" "nop" "nop" "nop" \
    "nop" "nop" "nop" "nop" "nop" "nop" \
    parm [al] modify exact [];
