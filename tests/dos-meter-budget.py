"""Host only: exercise the actual until(), meter, and speaker code with
a scripted clock. Not DOS execution, a CPU-speed estimate, or audible proof.
"""
from pathlib import Path
import subprocess, tempfile

root = Path(__file__).resolve().parents[1]


def section(name, start, end):
    source = (root / name).read_text()
    a = source.index(start)
    return source[a:source.index(end, a)]


code = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define __far
#define NO_EVENT 0x7fffffffL
#define MAX_SAMPLES (600UL * 44100UL)
#define FADE_STEPS 16
static unsigned char bda_data[256], meter_live, stopped, gate;
static unsigned screen[2000], saved[2000], count, ports[1024], ticks[1024];
#define MK_FP(seg,off) ((void*)((seg)==0x40 ? (void*)bda_data : (void*)(screen+(off)/2)))
static long now, meter_due;
static unsigned long fade_from=0xffffffffUL, fade_len;
static unsigned char fade_now;
static long clock_now(void) { now+=5000; return now; }
static unsigned inp(unsigned port) { assert(port==0x61); return gate; }
static void outp(unsigned port, unsigned v) {
    assert(count<1024);
    if(port==0x61) gate=v;
    ticks[count]=now/5000; ports[count++]=port*256+v;
}
static void dos_psg_write(unsigned v) { outp(0xc0,v); }
#include "fade.inc"
#include "dos-speaker.inc"
#include "dos-meters.inc"
''' + section('tandyplay.c','static unsigned char touched;', 'static int tandy_rom') + section(
    'tandyplay.c','static long chip_next_event', '/* The chip keeps') + section(
    'tandyplay.c','static void chip_fade', 'static void chip_loop_state') + section(
    'tandyplay.c','static void cleanup', 'static int tandy_score') + section(
    'stream.inc','static int until(', '/* Copy n bytes') + r'''
int main(void) {
    unsigned route, init, cols, enabled, i, n=0, rpt[1024], rtt[1024];
    for(cols=40;cols<=80;cols+=40) for(route=0;route<=1;route++)
    for(init=0;init<=2;init++) for(enabled=0;enabled<=1;enabled++) {
        bda_data[0x49]=cols==80?3:1; bda_data[0x4a]=cols;
        memset(screen,0x52,sizeof(screen)); memcpy(saved,screen,sizeof(saved));
        speaker=route; speaker_gate=init; gate=init|0xac;
        speaker_voice=-1; speaker_dirty=speaker_used=speaker_divisor=count=0;
        meter_wanted=enabled; touched=1; meter_start(); fade_reset();
        for(i=0;i<120;i++) {
            unsigned char regs[]={0x8e,15,0xaf,7,0x90,0xb1};
            unsigned k;
            if(i%4==1 || i%4==3) regs[5]=0xb0; /* tied: stay */
            if(i%4==2) { regs[4]=0x92; regs[5]=0xb0; }
            now=(long)((i*10+2)/3)*5000;
            for(k=0;k<sizeof(regs);k++) psg_write(psgf_byte(regs[k]));
            now-=5000; /* first read returns current event tick */
            assert(until((i+1)*735UL)==0);
            assert(now==(long)(((i+1)*10+2)/3)*5000);
            if(route) assert(speaker_voice==(int)((i/2)%2));
            if(enabled) assert(meter_due==(long)(i/3+1)*50000);
        }
        cleanup(); meter_stop();
        assert(gate==(init|0xac) && !memcmp(screen,saved,sizeof(screen)));
        assert(count==(route?241:724));
        if(!enabled) {
            n=count; memcpy(rpt,ports,sizeof(ports)); memcpy(rtt,ticks,sizeof(ticks));
        } else {
            assert(n==count && !memcmp(rpt,ports,n*sizeof(unsigned)));
            assert(!memcmp(rtt,ticks,n*sizeof(unsigned)));
        }
    }
    /* At tick 0: 220 samples round to 4,989 us, 221 to 5,012.
       Only the second has enough nominal slack to allow a poll. */
    for(i=220;i<=221;i++) {
        meter_wanted=1; meter_start(); now=-5000;
        assert(!until(i)); assert(meter_due==(i==221?50000:0)); meter_stop();
    }
    puts("host: 12 on/off pairs, 120 events each, equal port/tick traces; 220/221 sample gate OK");
}
'''
with tempfile.TemporaryDirectory() as d:
    exe = Path(d)/'budget'
    subprocess.run(['cc', '-std=c99', '-fsanitize=undefined', '-fno-sanitize-recover=all',
                    '-I', root, '-x', 'c', '-', '-o', exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
