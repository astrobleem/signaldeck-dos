/* 8-bit Sound Blaster PCM in real-mode DOS. Each IRQ completes one DMA
 * block while the application generates the next block in ordinary RAM. */
#include <bios.h>
#include <conio.h>
#include <ctype.h>
#include <dos.h>
#include <i86.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dos-sbmod.h"

#define SB_BLOCK 4096
#define BIOS_DAY 0x1800b0UL
static unsigned base,irq,mask,old_mask,vector,allocated;
static unsigned long physical;
static unsigned char __far *dma_buffer;
static void (__interrupt __far *previous)(void);
static volatile unsigned char completed;
static volatile unsigned long completed_tick;
static unsigned late_blocks;
static int active,error,installed;

static unsigned dos_flags(void);
#pragma aux dos_flags = "pushf" "pop ax" value [ax] modify exact [ax];
static unsigned dos_msw(void);
#pragma aux dos_msw = "db 0fh,1,0e0h" value [ax] modify exact [ax];

int dos_sb_real_mode(void)
{
    /* 8086-class high flags are ones; SMSW is not available there. */
    return (dos_flags()&0xf000U)==0xf000U || !(dos_msw()&1);
}

unsigned long dos_sb_ticks(void)
{
    long t=0;
    _bios_timeofday(_TIME_GETCLOCK,&t);
    return (unsigned long)t;
}

unsigned long dos_sb_elapsed(unsigned long start)
{
    unsigned long t=dos_sb_ticks();
    return t>=start?t-start:t+BIOS_DAY-start;
}

static int command(unsigned data)
{
    unsigned long start=dos_sb_ticks();
    while(inp(base+12)&128) if(dos_sb_elapsed(start)>2) return 0;
    outp(base+12,data);
    return 1;
}

static int config(void)
{
    const char *p=getenv("BLASTER");
    char *end;
    unsigned a=0,i=0,d=0;
    if(!p) return 0;
    while(*p) {
        unsigned field=(unsigned)toupper((unsigned char)*p++);
        unsigned n;
        while(field==' ' && *p) field=(unsigned)toupper((unsigned char)*p++);
        n=(unsigned)strtoul(p,&end,field=='A'?16:10);
        if(end==p) return 0;
        if(field=='A') a=n;
        if(field=='I') i=n;
        if(field=='D') d=n;
        p=end;
        while(*p==' ') ++p;
    }
    if(a<0x210 || a>0x280 || (a&15) || (i!=5 && i!=7) || d!=1) return 0;
    base=a;irq=i;
    return 1;
}

static void __interrupt __far on_irq(void)
{
    (void)inp(base+14);      /* acknowledge the 8-bit DSP interrupt */
    completed_tick=*(volatile unsigned long __far *)MK_FP(0x40,0x6c);
    completed=1;
    outp(0x20,0x20);        /* acknowledge the master PIC */
}

static int wait_block(void)
{
    unsigned long start;
    if(kbhit() && getch()==27) return 1;
    if(!active) return 0;
    /* Midnight resets the full BIOS count, not just its low word.
     * Sample after seeing completion so an intervening IRQ cannot
     * masquerade as a late block. */
    if(completed) {
        if(dos_sb_elapsed(completed_tick)>2) ++late_blocks;
        active=0;
        return 0;
    }
    start=dos_sb_ticks();
    while(!completed) {
        if(kbhit() && getch()==27) return 1;
        if(dos_sb_elapsed(start)>30) {
            error=1;
            return -1;
        }
    }
    active=0;
    return 0;
}

int dos_sb_open(unsigned *rate)
{
    unsigned long start, phys;
    unsigned delay, divisor;
    if(!config()) {
        puts("Set BLASTER for Sound Blaster: for example A220 I7 D1 T3.");
        return 0;
    }
    if(_dos_allocmem((2*SB_BLOCK+15)/16,&allocated)!=0) {
        puts("Not enough DOS memory for a Sound Blaster DMA buffer.");
        return 0;
    }
    phys=(unsigned long)allocated<<4;
    /* The 8237 cannot cross a physical 64 KiB page boundary. */
    if((phys&0xffffUL)>65536UL-SB_BLOCK) phys=(phys+65535UL)&~65535UL;
    physical=phys;
    dma_buffer=MK_FP((unsigned)(phys>>4),(unsigned)(phys&15));
    outp(base+6,1);
    for(delay=0;delay<64;++delay) (void)inp(base+6);
    outp(base+6,0);
    start=dos_sb_ticks();
    while(!(inp(base+14)&128)) if(dos_sb_elapsed(start)>2) goto no_dsp;
    if(inp(base+10)!=0xaa) goto no_dsp;
    divisor=(unsigned)(1000000UL / *rate);
    if(divisor>255 || !command(0x40) || !command(256-divisor) || !command(0xd1)) goto no_dsp;
    *rate=(unsigned)(1000000UL/divisor);
    mask=1U<<irq;vector=8+irq;
    previous=_dos_getvect(vector);
    _dos_setvect(vector,on_irq);
    _disable();
    old_mask=inp(0x21);
    outp(0x21,old_mask&~mask);
    _enable();
    installed=1;
    return 1;
no_dsp:
    _dos_freemem(allocated);
    puts("Sound Blaster DSP did not respond at the BLASTER port.");
    return 0;
}

int dos_sb_write(const unsigned char *buf,unsigned n)
{
    unsigned offset,count;
    int waited=wait_block();
    if(waited) return waited;
    if(n==0 || n>SB_BLOCK) {error=1;return -1;}
    _fmemcpy(dma_buffer,(const void __far *)buf,n);
    offset=(unsigned)physical;count=n-1;
    _disable();
    completed=0;
    outp(0x0a,5);             /* mask channel 1 */
    outp(0x0c,0);
    outp(0x0b,0x49);          /* single cycle, memory to device, DMA 1 */
    outp(2,offset&255);outp(2,offset>>8);
    outp(0x83,(unsigned)(physical>>16));
    outp(3,count&255);outp(3,count>>8);
    outp(0x0a,1);
    _enable();
    if(!command(0x14) || !command(count&255) || !command(count>>8)) {
        error=1;return -1;
    }
    active=1;
    return 0;
}

int dos_sb_error(void)
{
    return error;
}

int dos_sb_close(int drain)
{
    if(drain && wait_block()<0) error=1;
    if(installed) {
        (void)command(0xd0);       /* halt DMA before restoring DOS state */
        (void)command(0xd3);
        _disable();
        outp(0x0a,5);
        outp(0x21,inp(0x21)|mask);
        _enable();
        _dos_setvect(vector,previous);
        outp(0x21,(inp(0x21)&~mask)|(old_mask&mask));
        _dos_freemem(allocated);
        installed=0;
    }
    if(late_blocks) puts("Some audio blocks arrived late on this CPU.");
    return !error;
}
