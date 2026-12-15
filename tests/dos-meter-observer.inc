/* Optional emulator-only trace; see dos-meters.py. */
    static bool active=false;
    static unsigned long count=0;
    if (port==0x43 && val==0x34) active=true;
    if (active && count<100000 && (port==0x43 || port==0x42 || port==0x61 || port==0xc0 || port==0x40 || (port==0x20 && val==0x20))) {
        ++count;
        fprintf(stderr,"SDS %0.7f %02x %02x", (double)PIC_FullIndex(), (unsigned)port,(unsigned)val);
        if (port==0x20 || (port==0x43 && val==0x34)) {
            unsigned width=mem_readw(0x44a);
            fprintf(stderr," %u ",width);
            if (width==80||width==40)
                for(unsigned i=0;i<width;i++)
                    fprintf(stderr,"%04x",mem_readw(0xb8000+2*(width*21+i)));
        }
        fprintf(stderr,"\n");
    }
    if(port==0x43 && val==0x36) active=false;
