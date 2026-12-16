"""Drive the DOS MOD submit, IRQ, wait and close paths against a scripted BIOS day."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
sb = (root / 'dos-sbmod.c').read_text()
mod = (root / 'sdmodplay.c').read_text()
def section(src, start, end):
    return src[src.index(start):src.index(end, src.index(start))]
fixture = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#define __interrupt
#define __far
#define SD_MOD_DOS
#define MK_FP(seg,off) (&clocktick)
#define _fmemcpy memcpy
#define _TIME_GETCLOCK 0
static unsigned long clocktick, step;
static unsigned char out[8]={17,21}, ram[8];
static int stopped, esc, restored, freed, halted, speaker_off, irq_acked;
static void _bios_timeofday(int mode,long *v){
    assert(mode==0); *v=clocktick; clocktick=(clocktick+step)%0x1800b0UL;
}
static unsigned inp(unsigned p){return p==0x21?0x55:0;}
static void outp(unsigned p,unsigned v){
    if (p==0x20 && v==0x20) ++irq_acked;
    if (p==0x22c && v==0xd0) ++halted;
    if (p==0x22c && v==0xd3) ++speaker_off;
}
static int kbhit(void){return esc;}
static int getch(void){return 27;}
static void _disable(void){}
static void _enable(void){}
static void _dos_setvect(unsigned n,void (*fn)(void)){assert(n==15 && !fn); ++restored;}
static void _dos_freemem(unsigned b){assert(b==0x2000); ++freed;}
"""
fixture += section(sb, '#define SB_BLOCK', 'static unsigned dos_flags')
fixture += section(sb, 'unsigned long dos_sb_ticks', 'static int config')
fixture += section(sb, 'static void __interrupt', 'int dos_sb_open')
fixture += sb[sb.index('int dos_sb_write'):]
fixture += section(mod, 'static int submit(', 'static int stream(')
fixture += r"""
static void setup(void){
    memset(ram,0,sizeof ram);
    base=0x220; irq=7; mask=128; vector=15; allocated=0x2000;
    dma_buffer=ram; physical=0x20000; active=installed=1;
    step=completed=error=stopped=late_blocks=esc=0;
    freed=restored=halted=speaker_off=irq_acked=0;
}
static void cleanup(int drain,int success){
    assert(dos_sb_close(drain)==success);
    assert(freed==1 && restored==1 && halted==1 && speaker_off==1 && !installed);
}
static void ready(unsigned long when,unsigned long delay){
    setup(); clocktick=when; on_irq(); assert(irq_acked==1);
    clocktick=(when+delay)%BIOS_DAY;
    assert(submit(0,sizeof out) && active && !completed && !error && !stopped);
    assert(!memcmp(out,ram,sizeof out)); assert(late_blocks==(delay>2));
    on_irq(); cleanup(1,1);
}
int main(void){
    ready(BIOS_DAY-1,2); ready(BIOS_DAY-1,3);
    ready(0xffffUL,2); ready(0xffffUL,3);
    ready(22,2); ready(22,3);
    setup(); clocktick=BIOS_DAY-2; step=1;
    assert(!submit(0,sizeof out) && error && !stopped && !late_blocks);
    assert(clocktick==30 && !ram[0]); cleanup(0,0);
    setup(); clocktick=BIOS_DAY-1; esc=1;
    assert(!submit(0,sizeof out) && stopped && !error && !ram[0]); cleanup(0,1);
    puts("PASS: 2/3 tick boundary, 31 tick timeout, Esc and cleanup");
}
"""
with tempfile.TemporaryDirectory() as td:
    exe = Path(td) / 'sb'
    subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-O2','-fno-strict-aliasing',
                    '-fsanitize=undefined','-x','c','-','-o',str(exe)],
                   input=fixture,text=True,check=True)
    subprocess.run([str(exe)],check=True)
