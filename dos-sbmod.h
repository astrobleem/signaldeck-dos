/* Narrow real-mode DOS Sound Blaster backend; IRQ 5 or 7, 8-bit DMA 1. */
int dos_sb_real_mode(void);
unsigned long dos_sb_ticks(void);
unsigned long dos_sb_elapsed(unsigned long start);
int dos_sb_open(unsigned *rate);
int dos_sb_write(const unsigned char *buf, unsigned n);
int dos_sb_error(void);
int dos_sb_close(int drain);
